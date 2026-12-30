#!/usr/bin/env python3
"""Measure repeatable OpenCore ARM64 picker smoke paths under QEMU TCG.

This benchmark does not measure ARM64 instruction execution inside OpenCore.
It records picker startup and the two currently testable routing outcomes.
"""

import argparse
import csv
import datetime as dt
import hashlib
import json
import math
import os
import platform
import random
import statistics
import subprocess
import sys
import time
from pathlib import Path


repo = Path(__file__).resolve().parents[2]
default_harness = repo.parent / "arm64-extension"
default_efi = repo / "UDK/Build/OpenCorePkg/DEBUG_XCODE5/X64/OpenCore.efi"
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument(
    "--harness-root", type=Path, default=default_harness,
    help="Path to the local VM/test harness (default: sibling arm64-extension)",
)
parser.add_argument(
    "--opencore", type=Path, default=default_efi,
    help="OpenCore EFI to test (default: current XCODE5 DEBUG X64 build)",
)
parser.add_argument("--runs", type=int, default=10, help="Measured runs per case")
parser.add_argument("--warmups", type=int, default=2, help="Unrecorded warmups per case")
parser.add_argument("--seed", type=int, default=20261230,
                    help="PRNG seed used to interleave case order reproducibly")
parser.add_argument(
    "--case", action="append", choices=("provider_absent", "provider_policy_denied"),
    help="Limit the matrix to a case; repeat to select multiple (default: both)",
)
parser.add_argument("--output-dir", type=Path, default=Path(__file__).resolve().parent / "results")
parser.add_argument("--timeout", type=float, default=90.0,
                    help="Maximum wall time for one harness invocation")
args = parser.parse_args()

harness = args.harness_root.resolve(strict=True)
test = harness / "tests/test-auto-route.py"
opencore = args.opencore.resolve(strict=True)
qemu_x64 = harness.parent / "qemu-build/qemu-system-x86_64"
if not qemu_x64.is_file():
    qemu_x64 = Path("/usr/local/bin/qemu-system-x86_64")
qemu_x64 = qemu_x64.resolve(strict=True)
for path in (test, qemu_x64):
    if not path.exists():
        raise SystemExit(f"Required benchmark input is missing: {path}")
if args.runs < 1 or args.warmups < 0:
    raise SystemExit("--runs must be positive and --warmups cannot be negative")
if args.timeout <= 0:
    raise SystemExit("--timeout must be positive")

all_cases = {
    # This exercises Auto mode without a loaded protocol provider.
    "provider_absent": ["--without-provider"],
    # A provider is loaded, but the firmware exposes no valid SecureBoot=0
    # variable, so OpenCore must withhold dispatch before listing the target.
    "provider_policy_denied": ["--expect-policy-denial"],
}
selected = args.case or list(all_cases)
cases = {name: all_cases[name] for name in selected}


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def git_revision(path):
    try:
        result = subprocess.run(
            ["git", "-C", str(path), "rev-parse", "HEAD"],
            text=True, capture_output=True, timeout=5, check=True,
        )
        return result.stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return None


def nearest_rank(values, percentile):
    ordered = sorted(values)
    return ordered[max(0, math.ceil(percentile * len(ordered)) - 1)]


def summarize(values):
    ordered = sorted(values)
    mean = statistics.mean(ordered)
    sd = statistics.stdev(ordered) if len(ordered) > 1 else 0.0
    return {
        "n": len(ordered),
        "min": ordered[0],
        "mean": mean,
        "median": statistics.median(ordered),
        "p95_nearest_rank": nearest_rank(ordered, 0.95),
        "max": ordered[-1],
        "stdev_sample": sd,
        "coefficient_of_variation_pct": (sd / mean * 100.0) if mean else 0.0,
    }


def as_text(value):
    if isinstance(value, bytes):
        return value.decode(errors="replace")
    return value or ""


timestamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
args.output_dir.mkdir(parents=True, exist_ok=True)
json_path = args.output_dir / f"opencore-picker-smoke-{timestamp}.json"
csv_path = args.output_dir / f"opencore-picker-smoke-{timestamp}.csv"
log_dir = args.output_dir / f"opencore-picker-smoke-{timestamp}-logs"
log_dir.mkdir(parents=True, exist_ok=True)

# Interleave every case across each warmup and measurement round. The seeded
# shuffle avoids always giving one case the same first/last position while
# preserving a reproducible schedule for review.
rng = random.Random(args.seed)
schedule = []
for phase, count in (("warmup", args.warmups), ("measured", args.runs)):
    for iteration in range(1, count + 1):
        round_cases = list(cases)
        rng.shuffle(round_cases)
        schedule.extend((phase, iteration, case) for case in round_cases)

records = []
for order, (phase, iteration, case) in enumerate(schedule, start=1):
    metrics_path = log_dir / f"{order:03d}-{case}.json"
    case_log = log_dir / f"{order:03d}-{case}.serial.log"
    command = [
        sys.executable, str(test), str(opencore), *cases[case],
        "--metrics-json", str(metrics_path),
    ]
    started = time.perf_counter_ns()
    error = None
    try:
        completed = subprocess.run(
            command, cwd=harness, text=True, capture_output=True,
            timeout=args.timeout, check=False,
        )
        return_code = completed.returncode
        stdout = completed.stdout
        stderr = completed.stderr
    except subprocess.TimeoutExpired as stopped:
        return_code = None
        stdout = as_text(stopped.stdout)
        stderr = as_text(stopped.stderr)
        error = f"timeout after {args.timeout:.3f} seconds"
    except OSError as failure:
        return_code = None
        stdout = ""
        stderr = ""
        error = f"could not start harness: {failure}"
    wall_ms = (time.perf_counter_ns() - started) / 1e6

    serial_source = harness / "build/auto-route-vm.log"
    if serial_source.is_file():
        case_log.write_bytes(serial_source.read_bytes())
    metric_data = {}
    if metrics_path.is_file():
        try:
            metric_data = json.loads(metrics_path.read_text())
        except (OSError, json.JSONDecodeError) as failure:
            error = f"invalid metrics JSON: {failure}"
    # The current upstream sibling fixture asks for the policy-marker time
    # only after it has already waited for the picker marker. That duration
    # therefore measures a later host poll, not the policy decision itself.
    # Keep the fixture's raw JSON file for audit, but exclude this field from
    # the aggregated data so it cannot be mistaken for an event timestamp.
    if case == "provider_policy_denied":
        metric_data.pop("qemu_start_to_policy_ms", None)
    metric_data.pop("poll_interval_ms", None)

    success = return_code == 0 and error is None and bool(metric_data)
    record = {
        "order": order,
        "phase": phase,
        "iteration": iteration,
        "case": case,
        "status": "pass" if success else "fail",
        "return_code": return_code,
        "error": error,
        "script_wall_ms": wall_ms,
        "metrics_file": str(metrics_path.relative_to(args.output_dir)),
        "serial_log_file": str(case_log.relative_to(args.output_dir)) if case_log.exists() else None,
        "stdout": stdout[-4000:],
        "stderr": stderr[-4000:],
        **metric_data,
    }
    records.append(record)
    timing_kind = "warmup" if phase == "warmup" else f"run {iteration}"
    print(
        f"{order:03d}/{len(schedule):03d} {case} {timing_kind}: "
        f"{record['status']} {wall_ms:.1f} ms"
        + (f" ({error})" if error else ""),
        flush=True,
    )


summary = {}
for case in cases:
    measured = [row for row in records if row["case"] == case and row["phase"] == "measured"]
    good = [row for row in measured if row["status"] == "pass"]
    fields = sorted({
        key for row in measured for key, value in row.items()
        if key.endswith("_ms") and key != "poll_interval_ms" and isinstance(value, (int, float))
    })
    summary[case] = {
        "attempted": len(measured),
        "passed": len(good),
        "failed": len(measured) - len(good),
        "warmup_attempted": sum(
            row["case"] == case and row["phase"] == "warmup" for row in records
        ),
        "warmup_failed": sum(
            row["case"] == case and row["phase"] == "warmup" and row["status"] != "pass"
            for row in records
        ),
        "metrics_ms": {},
    }
    for field in fields:
        values = [row[field] for row in good if field in row]
        if values:
            summary[case]["metrics_ms"][field] = summarize(values)

qemu_version = subprocess.run(
    [str(qemu_x64), "--version"], text=True, capture_output=True,
    timeout=10, check=True,
).stdout.splitlines()[0]
firmware_code = harness / "build/qemu-edk2/edk2-x86_64-code.fd"
firmware_vars = harness / "build/qemu-edk2/edk2-i386-vars.fd"
metadata = {
    "schema_version": 2,
    "created_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
    "runs_per_case": args.runs,
    "warmups_per_case": args.warmups,
    "case_order_seed": args.seed,
    "case_schedule": [
        {"order": index, "phase": phase, "iteration": iteration, "case": case}
        for index, (phase, iteration, case) in enumerate(schedule, start=1)
    ],
    "host": {
        "platform": platform.platform(),
        "machine": platform.machine(),
        "processor": platform.processor(),
        "logical_cpu_count": os.cpu_count(),
        "python": sys.version,
    },
    "build": {
        "opencore_path": str(opencore),
        "opencore_sha256": sha256(opencore),
        "opencore_repo_revision": git_revision(repo),
        "harness_root": str(harness),
        "harness_repo_revision": git_revision(harness),
        "qemu_x86_64_path": str(qemu_x64),
        "qemu_x86_64_version": qemu_version,
        "firmware_code_path": str(firmware_code) if firmware_code.exists() else None,
        "firmware_code_sha256": sha256(firmware_code) if firmware_code.is_file() else None,
        "firmware_vars_path": str(firmware_vars) if firmware_vars.exists() else None,
        "firmware_vars_sha256": sha256(firmware_vars) if firmware_vars.is_file() else None,
    },
    "measurement": {
        "clock": "time.perf_counter_ns (host monotonic clock)",
        "script_wall_ms_includes": "fixture preparation, QEMU/OVMF startup, OpenCore picker and teardown",
        "qemu_start_to_picker_ms": "host-observed interval from QEMU process start to serial marker",
        "poll_interval_ms": 5,
        "limitations": [
            "Serial marker timing is quantized by a 5 ms host polling interval; small differences are not reliable.",
            "These cases measure OpenCore picker startup and routing policy only, not CPU throughput.",
            "The current provider does not execute ARM64 instructions inside OpenCore.",
            "No positive provider handoff is measured because this OVMF setup does not expose a valid SecureBoot=0 variable.",
            "Do not compare these smoke times to a native x86 system or to macOS workload performance.",
        ],
    },
    "summary": summary,
    "records": records,
}
json_path.write_text(json.dumps(metadata, indent=2) + "\n")
csv_fields = sorted({key for row in records for key in row})
with csv_path.open("w", newline="") as output:
    writer = csv.DictWriter(output, fieldnames=csv_fields, extrasaction="ignore")
    writer.writeheader()
    writer.writerows(records)

print(f"Wrote {json_path}")
print(f"Wrote {csv_path}")
print(f"Raw VM logs: {log_dir}")
for case, values in summary.items():
    print(f"{case}: {values['passed']}/{values['attempted']} passed, {values['failed']} failed")
    for field, stats in values["metrics_ms"].items():
        print(
            f"  {field}: median={stats['median']:.2f} ms "
            f"p95={stats['p95_nearest_rank']:.2f} ms "
            f"min={stats['min']:.2f} max={stats['max']:.2f} "
            f"SD={stats['stdev_sample']:.2f} CV={stats['coefficient_of_variation_pct']:.2f}%"
        )

if any(value["failed"] or value["warmup_failed"] for value in summary.values()):
    raise SystemExit("One or more smoke runs failed; raw results were preserved.")
