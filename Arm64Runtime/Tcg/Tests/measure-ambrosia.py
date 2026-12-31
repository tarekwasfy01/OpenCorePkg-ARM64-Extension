#!/usr/bin/env python3
"""Repeat the EFI firmware probe and record raw diagnostic counters."""
import argparse
import json
import re
import statistics
import subprocess
import time
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--runs", type=int, default=3)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
if not 1 <= args.runs <= 100:
    parser.error("--runs must be between 1 and 100")
script = Path(__file__).with_name("run-efi.sh")
samples = []
for _ in range(args.runs):
    start = time.monotonic_ns()
    run = subprocess.run(["sh", str(script)], capture_output=True, text=True)
    wall_ns = time.monotonic_ns() - start
    probe = re.search(r"Ambrosia probe steps=([0-9A-F]+) pc=([0-9A-F]+) opcode=([0-9A-F]+) exit=([0-9A-F]+)", run.stdout)
    metrics = re.search(r"Ambrosia metrics tsc=([0-9A-F]+) translations=([0-9A-F]+) hits=([0-9A-F]+)", run.stdout)
    if run.returncode or not probe or not metrics or "PASS Ambrosia probe complete" not in run.stdout:
        raise SystemExit("EFI probe failed: " + run.stderr[-2000:] + run.stdout[-2000:])
    steps, pc, opcode, reason = (int(x, 16) for x in probe.groups())
    ticks, translations, hits = (int(x, 16) for x in metrics.groups())
    samples.append(dict(steps=steps, pc=pc, opcode=opcode, exit=reason,
                        tsc_ticks=ticks, translations=translations, cache_hits=hits,
                        harness_wall_ns=wall_ns))
result = {
    "scope": "EFI diagnostic under QEMU; no macOS boot or native baseline",
    "samples": samples,
    "median_tsc_ticks": statistics.median(s["tsc_ticks"] for s in samples),
    "median_harness_wall_ns": statistics.median(s["harness_wall_ns"] for s in samples),
}
args.output.write_text(json.dumps(result, indent=2) + "\n")
