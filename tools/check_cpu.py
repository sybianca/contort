# SPDX-License-Identifier: AGPL-3.0-only
"""Validate a complete contort-bench full CSV without discarding outliers."""
import csv
import itertools
import math
import sys

expected = set(itertools.product((2, 4, 8), (44100, 48000, 96000, 192000), (32, 128, 512)))
failed = []
with open(sys.argv[1], newline="", encoding="utf-8") as stream:
    for row in csv.DictReader(stream):
        key = tuple(int(row[k]) for k in ("factor", "rate", "block"))
        if key not in expected:
            raise SystemExit(f"Duplicate or invalid case {key}")
        expected.remove(key)
        p99, peak, checksum = (float(row[k]) for k in ("p99_percent", "max_percent", "checksum"))
        limit = 25 if key == (4, 48000, 128) else 80
        if not (0 < p99 <= peak < 100 and p99 < limit and math.isfinite(checksum)):
            failed.append((key, p99, peak))
print(f"{36-len(expected)} cases, {len(failed)} failures, {len(expected)} missing")
for key, p99, peak in failed:
    print(f"{key}: p99={p99}% peak={peak}%")
sys.exit(int(bool(expected or failed)))
