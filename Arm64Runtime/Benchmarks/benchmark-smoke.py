#!/usr/bin/env python3
"""Repeat local OpenCore ARM64-routing smoke tests and record host timings."""

import argparse
import csv
import datetime as dt
import json
import math
import os
import platform
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path


repo = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument(
    "--harness-root", type=Path, default=repo.parent / "arm64-extension",
    help="Path to the local VM/test harness (default: sibling arm64-extension)",
)
parser.add_argument("--runs", type=int, default=5, help="Measured runs per case")
parser.add_argument("--warmups", type=int, default=1, help="Unrecorded warmups per case")
parser.add_argument("--output-dir", type=Path, default=Path(__file__).resolve().parent / "results")
args = parser.parse_args()

harness = args.harness_root.resolve(strict=True)
test = harness / "tests/test-auto-route.py"
opencore = harness / "build/OpenCore-patched.efi"
strict_ovmf = harness / "build/debian-ovmf"
qemu_x64 = harness.parent / "qemu-build/qemu-system-x86_64"
qemu_arm64 = harness.parent / "qemu-build/qemu-system-aarch64"
for path in (test, opencore, strict_ovmf, qemu_x64, qemu_arm64):
    if not path.exists():
        raise SystemExit(f"Required benchmark input is missing: {path}")
if args.runs < 1 or args.warmups < 0:
    raise SystemExit("--runs must be positive and --warmups cannot be negative")

cases = {
    "provider_handoff": ["--ovmf-directory", str(strict_ovmf)],
    "provider_absent": ["--without-provider", "--ovmf-directory", str(strict_ovmf)],
    "policy_denied": ["--expect-policy-denial"],
}
records = []

with tempfile.TemporaryDirectory(prefix="oc-arm64-bench-") as temporary:
    temporary = Path(temporary)
    for case, options in cases.items():
        for iteration in range(args.warmups + args.runs):
            metrics_path = temporary / f"{case}-{iteration}.json"
            command = [
                sys.executable, str(test), str(opencore), *options,
                "--metrics-json", str(metrics_path),
            ]
            started = time.perf_counter_ns()
            completed = subprocess.run(
                command, cwd=harness, text=True, capture_output=True,
                timeout=90, check=False,
            )
            wall_ms = (time.perf_counter_ns() - started) / 1e6
            if completed.returncode != 0:
                raise SystemExit(
                    f"{case} iteration {iteration + 1} failed ({completed.returncode})\n"
                    f"stdout:\n{completed.stdout}\nstderr:\n{completed.stderr}"
                )
            if not metrics_path.exists():
                raise SystemExit(f"{case} did not emit phase metrics")
            metrics = json.loads(metrics_path.read_text())
            if iteration >= args.warmups:
                records.append({
                    "case": case,
                    "run": iteration - args.warmups + 1,
                    "script_wall_ms": wall_ms,
                    **metrics,
                })
            print(f"{case}: {'warmup' if iteration < args.warmups else f'run {iteration - args.warmups + 1}'} "
                  f"{wall_ms:.1f} ms", flush=True)

timestamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
args.output_dir.mkdir(parents=True, exist_ok=True)
json_path = args.output_dir / f"opencore-smoke-{timestamp}.json"
csv_path = args.output_dir / f"opencore-smoke-{timestamp}.csv"

summary = {}
for case in cases:
    case_rows = [row for row in records if row["case"] == case]
    fields = sorted({key for row in case_rows for key, value in row.items()
                     if key.endswith("_ms") and isinstance(value, (int, float))})
    summary[case] = {}
    for field in fields:
        values = [row[field] for row in case_rows if field in row]
        ordered = sorted(values)
        summary[case][field] = {
            "n": len(values),
            "min": min(values),
            "median": statistics.median(values),
            "p95_nearest_rank": ordered[max(0, math.ceil(0.95 * len(ordered)) - 1)],
            "max": max(values),
            "stdev_sample": statistics.stdev(values) if len(values) > 1 else 0.0,
        }

qemu_version = subprocess.run(
    [str(qemu_x64), "--version"], text=True, capture_output=True, check=True
).stdout.splitlines()[0]
metadata = {
    "created_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
    "runs_per_case": args.runs,
    "warmups_per_case": args.warmups,
    "host": {
        "platform": platform.platform(),
        "machine": platform.machine(),
        "processor": platform.processor(),
        "logical_cpu_count": os.cpu_count(),
    },
    "qemu_version": qemu_version,
    "qemu_x86_64": str(qemu_x64),
    "qemu_aarch64": str(qemu_arm64),
    "firmware": "Debian OVMF secureboot/strictnx for allowed test route; default EDK2 vars for policy denial",
    "records": records,
    "summary": summary,
    "limits": [
        "The provider stages and checks the ARM64 EFI file, then executes a tiny native x86-64 code page.",
        "No ARM64 guest instruction is executed inside OpenCore in these measurements.",
        "provider_handoff also runs the ARM64 EFI probe in a separate qemu-system-aarch64 process; its time is reported separately.",
        "Times are host wall-clock observations with 5 ms polling of the serial log, not guest cycle counts.",
    ],
}
json_path.write_text(json.dumps(metadata, indent=2) + "\n")
csv_fields = sorted({key for row in records for key in row})
with csv_path.open("w", newline="") as output:
    writer = csv.DictWriter(output, fieldnames=csv_fields)
    writer.writeheader()
    writer.writerows(records)

print(f"Wrote {json_path}")
print(f"Wrote {csv_path}")
for case, fields in summary.items():
    print(f"{case}: " + ", ".join(
        f"{field} median={values['median']:.2f} ms p95={values['p95_nearest_rank']:.2f} ms"
        for field, values in fields.items()
    ))
