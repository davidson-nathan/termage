#!/usr/bin/env python3
"""Require immutable GitHub-owned actions or local reusable workflows."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parent.parent
errors = []
for workflow in sorted((root / ".github/workflows").glob("*.y*ml")):
    for number, line in enumerate(workflow.read_text().splitlines(), 1):
        match = re.match(r"^\s*(?:-\s*)?uses:\s*(\S+)", line)
        if not match:
            continue
        reference = match.group(1).strip("'\\\"")
        if reference.startswith("./.github/workflows/"):
            if (root / reference).is_file():
                continue
        elif re.fullmatch(r"actions/[A-Za-z0-9_-]+@[0-9a-f]{40}", reference):
            continue
        errors.append(f"{workflow.relative_to(root)}:{number}: {reference}")

if errors:
    print("Unpinned, external or missing workflow references:", *errors, sep="\n", file=sys.stderr)
    sys.exit(1)
print("Workflow action references are pinned GitHub actions or local workflows.")
