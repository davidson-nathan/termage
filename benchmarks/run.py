#!/usr/bin/env python3
"""Run the Termage render benchmark and summarize repeated measurements."""
import argparse
import hashlib
import json
import math
import os
import platform
import statistics
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

import csv_report

ROOT = Path(__file__).resolve().parents[1]
SUITES = json.loads((Path(__file__).parent / "suites.json").read_text())
PROTOCOLS = {"blockfit", "halfblock", "dot-cell", "kitty", "iterm2", "sixel"}


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def git(*args):
    p = subprocess.run(["git", "-C", str(ROOT), *args], check=False, capture_output=True)
    return p.stdout if p.returncode == 0 else b""


def metadata(binaries, suite, options):
    return {
        "timestamp_utc": datetime.now(timezone.utc).isoformat(),  # noqa: UP017  # Python 3.10 compatibility
        "platform": platform.platform(),
        "machine": platform.machine(),
        "python": platform.python_version(),
        "git_head": git("rev-parse", "HEAD").decode().strip(),
        "git_status": git("status", "--porcelain=v1").decode(),
        "staged_diff_sha256": hashlib.sha256(git("diff", "--cached", "--binary")).hexdigest(),
        "unstaged_diff_sha256": hashlib.sha256(git("diff", "--binary")).hexdigest(),
        "binaries": {k: {"path": str(v), "sha256": digest(v)} for k, v in binaries.items()},
        "suite": suite, "options": options,
        # Record settings that can affect backend selection without exposing SSH details.
        "termage_environment": {k: v for k, v in os.environ.items() if k.startswith("TERMAGE_")},
        "ssh_present": any(os.environ.get(k) for k in ("SSH_TTY", "SSH_CONNECTION", "SSH_CLIENT")),
    }


def measure(binary, options, mode, workload):
    cmd = [str(binary), "--protocol", "all", "--mode", mode, "--workload", workload,
           "--cols", str(options["cols"]), "--rows", str(options["rows"]),
           "--frames", str(options["frames"]), "--warmup", str(options["warmup"]), "--json"]
    p = subprocess.run(cmd, check=False, capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(f"{binary} exited {p.returncode}: {p.stderr.strip()}")
    try:
        backends = json.loads(p.stdout)["backends"]
        if len(backends) != len(PROTOCOLS) or {b["protocol"] for b in backends} != PROTOCOLS:
            raise ValueError("missing or duplicate backend")
        for b in backends:
            if (b["mode"], b["workload"], b["cols"], b["rows"], b["frames"], b["warmup"]) != (
                    mode, workload, options["cols"], options["rows"], options["frames"], options["warmup"]):
                raise ValueError("benchmark settings differ from requested settings")
            for field in ("median_cpu_ms", "p95_cpu_ms", "median_wall_ms", "p95_wall_ms", "bytes_per_frame"):
                if not math.isfinite(b[field]) or b[field] < 0:
                    raise ValueError(f"invalid {field}")
        return backends
    except (ValueError, KeyError, TypeError) as exc:
        raise RuntimeError(f"Invalid benchmark output from {binary}: {exc}") from exc


def summarize(runs):
    groups = {}
    for run in runs:
        for b in run["backends"]:
            key = (run["mode"], run["workload"], b["protocol"])
            groups.setdefault(key, {}).setdefault(run["version"], []).append(b)
    rows = []
    for (mode, workload, protocol), versions in groups.items():
        row = {"mode": mode, "workload": workload, "protocol": protocol}
        for version, samples in versions.items():
            for field in ("median_cpu_ms", "p95_cpu_ms", "median_wall_ms", "p95_wall_ms", "bytes_per_frame"):
                row[f"{version}_{field}"] = statistics.median(b[field] for b in samples)
            row[f"{version}_runs"] = len(samples)
        if "baseline" in versions:
            old = row["baseline_median_cpu_ms"]
            row["cpu_reduction_pct"] = 100 * (1 - row["current_median_cpu_ms"] / old) if old else None
        rows.append(row)
    return sorted(rows, key=lambda r: (r["mode"], r["workload"], r["protocol"]))


def report_rows(runs, meta):
    settings = json.dumps(meta["options"], separators=(",", ":"))
    refs = {v: b["sha256"] for v, b in meta["binaries"].items()}
    metrics = {"median_cpu_ms": "ms", "p95_cpu_ms": "ms", "median_wall_ms": "ms",
               "p95_wall_ms": "ms", "bytes_per_frame": "bytes/frame"}
    for r in summarize(runs):
        for metric, unit in metrics.items():
            yield csv_report.row(metric, unit, r.get("baseline_" + metric), r["current_" + metric],
                                 timestamp_utc=meta["timestamp_utc"], suite="render", mode=r["mode"],
                                 workload=r["workload"], backend=r["protocol"], baseline_ref=refs.get("baseline"),
                                 current_ref=refs["current"], settings=settings)


def write_raw(out, runs, meta):
    out.mkdir(parents=True, exist_ok=False)
    (out / "runs.json").write_text(json.dumps(runs, indent=2) + "\n")
    (out / "metadata.json").write_text(json.dumps(meta, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--current", required=True, type=Path, help="current bench_render executable")
    parser.add_argument("--baseline", type=Path, help="optional comparable baseline executable")
    parser.add_argument("--suite", choices=SUITES, default="standard")
    parser.add_argument("--output", type=Path, help="new CSV file; existing files are never overwritten")
    parser.add_argument("--raw-dir", type=Path, help="optional new directory for raw JSON and metadata")
    args = parser.parse_args()
    binaries = {"current": args.current.resolve()}
    if args.baseline:
        binaries["baseline"] = args.baseline.resolve()
    for path in binaries.values():
        if not path.is_file() or not os.access(path, os.X_OK):
            parser.error(f"not an executable: {path}")
    options = SUITES[args.suite]
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")  # noqa: UP017  # Python 3.10 compatibility
    out = args.output or Path(__file__).parent / "results" / (stamp + "-render.csv")
    meta = metadata(binaries, args.suite, options)
    runs = []
    # Alternate order to reduce systematic thermal and background-load bias.
    for rep in range(options["repetitions"]):
        order = list(binaries)
        if rep % 2:
            order.reverse()
        for mode, workload in options["cases"]:
            for version in order:
                backends = measure(binaries[version], options, mode, workload)
                runs.append({"rep": rep, "version": version, "mode": mode, "workload": workload, "backends": backends})
        print(f"Completed repetition {rep + 1}/{options['repetitions']}", flush=True)
    csv_report.write(out, report_rows(runs, meta))
    if args.raw_dir:
        write_raw(args.raw_dir, runs, meta)
    print(f"Results: {out.resolve()}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError) as exc:
        sys.exit(f"bench: {exc}")
