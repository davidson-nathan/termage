"""Shared, single-file CSV output for benchmark summaries."""
import csv
from pathlib import Path

FIELDS = ("timestamp_utc", "suite", "mode", "workload", "backend", "metric", "unit",
          "baseline", "current", "reduction_pct", "baseline_ref", "current_ref", "settings")


def row(metric, unit, baseline, current, **context):
    reduction = 100 * (1 - current / baseline) if baseline and current is not None else None
    return dict(context, metric=metric, unit=unit, baseline=baseline, current=current,
                reduction_pct=reduction)


def write(path, rows):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=FIELDS)
        writer.writeheader()
        for item in rows:
            writer.writerow({key: f"{value:.6f}".rstrip("0").rstrip(".") if isinstance(value, float)
                             else value for key, value in item.items()})
