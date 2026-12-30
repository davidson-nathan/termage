#!/usr/bin/env python3
"""Explicit retention and promotion of quality runs."""
import argparse
import csv
import hashlib
import json
import re
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
RESULTS = HERE / "results"
BASELINES = HERE / "baselines"


def load_run(path):
    path = path.resolve()
    if not path.is_dir() or not (path / "results.json").is_file():
        raise ValueError("run must contain results.json")
    data = json.loads((path / "results.json").read_text())
    if not isinstance(data.get("results"), list) or not data["results"]:
        raise ValueError("run has no results")
    return path, data


def promote(run, name, notes):
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,79}", name):
        raise ValueError("name must be 1–80 lowercase letters, digits or hyphens")
    run, data = load_run(run)
    created = data.get("created_utc")
    if created:
        stamp = datetime.fromisoformat(created)
        if stamp.tzinfo is None:
            raise ValueError("created_utc must include timezone")
        date_source = "run timestamp"
    else:
        stamp = datetime.fromtimestamp((run / "results.json").stat().st_mtime, timezone.utc)
        date_source = "results.json modification time"
    day = stamp.astimezone(timezone.utc).date().isoformat()
    target = BASELINES / day / name
    target.mkdir(parents=True, exist_ok=False)
    records = [{k:v for k,v in r.items() if k not in ("preview", "difference", "reference")}
               for r in data["results"]]
    manifest = {k:v for k,v in data.items() if k != "results"}
    manifest.update({"schema_version": 1, "name": name, "date_source": date_source,
                     "promoted_utc": datetime.now(timezone.utc).isoformat(),
                     "source_results_sha256": hashlib.sha256((run/"results.json").read_bytes()).hexdigest(),
                     "results": records})
    (target/"manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    with (target/"metrics.csv").open("w", newline="") as f:
        fields = list(dict.fromkeys(k for r in records for k in r))
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        writer.writerows(records)
    (target/"summary.md").write_text(f"# {name}\n\nRun date (UTC) {day}\n\n"
        f"Results recorded {len(records)}\n\n## Notes\n\n{notes or 'No observations recorded.'}\n")
    return target


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="action", required=True)
    promote_p = sub.add_parser("promote", help="export text results to dated baselines")
    promote_p.add_argument("run", type=Path, help="path to a generated run directory")
    promote_p.add_argument("--name", required=True)
    promote_p.add_argument("--notes", default="")
    keep = sub.add_parser("keep", help="mark a local run for retention")
    keep.add_argument("run", type=Path)
    sub.add_parser("list", help="list promoted baselines")
    args = p.parse_args()
    try:
        if args.action == "promote":
            print(promote(args.run, args.name, args.notes))
        elif args.action == "keep":
            run, _ = load_run(args.run)
            (run/".keep").touch(exist_ok=True)
            print(run)
        else:
            if BASELINES.exists():
                for path in sorted(BASELINES.glob("*/*/manifest.json")):
                    print(path.parent.relative_to(BASELINES))
    except (ValueError, OSError, KeyError) as exc:
        p.exit(1, f"error: {exc}\n")


if __name__ == "__main__":
    main()
