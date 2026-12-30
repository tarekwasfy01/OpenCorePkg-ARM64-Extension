#!/usr/bin/env python3
"""Compare equal x86-64/AArch64 EFI workloads under local QEMU TCG."""

import argparse
import csv
import datetime as dt
import json
import math
import os
import platform
import shutil
import statistics
import subprocess
import tempfile
import time
from pathlib import Path


repo = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--harness-root", type=Path, default=repo.parent / "arm64-extension")
parser.add_argument("--runs", type=int, default=5)
parser.add_argument("--warmups", type=int, default=1)
parser.add_argument("--output-dir", type=Path, default=Path(__file__).resolve().parent / "results")
args = parser.parse_args()
if args.runs < 1 or args.warmups < 0:
    raise SystemExit("--runs must be positive and --warmups cannot be negative")

harness = args.harness_root.resolve(strict=True)
build = harness / "build/cpu-benchmark"
build_script = harness / "tests/build-cpu-benchmark.sh"
qemu_root = harness.parent / "qemu-build"
qemu_data = harness.parent / "qemu-11.2.0/pc-bios"
firmware = harness / "build/qemu-edk2"
subprocess.run(["sh", str(build_script)], cwd=harness, check=True)

cases = {
    "x64": {
        "qemu": qemu_root / "qemu-system-x86_64",
        "payload": build / "CpuBenchmarkX64.efi",
        "boot_path": "EFI/BOOT/BOOTX64.EFI",
        "esp": build / "esp-x64",
    },
    "arm64": {
        "qemu": qemu_root / "qemu-system-aarch64",
        "payload": build / "CpuBenchmarkArm64.efi",
        "boot_path": "EFI/BOOT/BOOTAA64.EFI",
        "esp": build / "esp-arm64",
    },
}
for case in cases.values():
    for key in ("qemu", "payload"):
        if not case[key].is_file():
            raise SystemExit(f"Required benchmark input is missing: {case[key]}")
    case["esp"].mkdir(parents=True, exist_ok=True)
    destination = case["esp"] / case["boot_path"]
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(case["payload"], destination)

arith_count = 30_000_000
branch_count = 12_000_000
float_count = 20_000_000
pointer_count = 8_000_000
memory_bytes = 262_144 * 8 * 2 * 24
poll_ms = 1
records = []


def command_for(arch, variables_path, log_path):
    case = cases[arch]
    base = [
        str(case["qemu"]), "-L", str(qemu_data), "-accel", "tcg",
        "-cpu", "max", "-m", "256",
        "-display", "none", "-nic", "none", "-serial", f"file:{log_path}",
        "-monitor", "none",
    ]
    if arch == "x64":
        return base + [
            "-M", "q35",
            "-drive", f"if=pflash,format=raw,readonly=on,file={firmware / 'edk2-x86_64-code.fd'}",
            "-drive", f"if=pflash,format=raw,file={variables_path}",
            "-drive", f"format=raw,file=fat:rw:{case['esp']}",
        ]
    return base + [
        "-M", "virt,gic-version=3,virtualization=on,highmem-ecam=off,msi=gicv2m",
        "-cpu", "max,sve=off,sme=off", "-bios", str(firmware / "edk2-aarch64-code.fd"),
        "-drive", f"format=raw,if=none,id=guestesp,file=fat:rw:{case['esp']}",
        "-device", "virtio-blk-device,drive=guestesp",
    ]


def run_case(arch, iteration, temporary):
    log_path = temporary / f"{arch}-{iteration}.serial.log"
    stderr_path = temporary / f"{arch}-{iteration}.stderr.log"
    vars_path = temporary / f"{arch}-{iteration}.vars.fd"
    if arch == "x64":
        shutil.copyfile(firmware / "edk2-i386-vars.fd", vars_path)
        with vars_path.open("ab") as output:
            output.write(b"\xff" * (512 * 1024 - vars_path.stat().st_size))

    start_name = f"CPU-BENCH-{arch.upper()}-START"
    markers = {
        "start": start_name,
        "arithmetic": f"CPU-BENCH-{arch.upper()}-ARITH-DONE",
        "branch": f"CPU-BENCH-{arch.upper()}-BRANCH-DONE",
        "float": f"CPU-BENCH-{arch.upper()}-FLOAT-DONE",
        "memory": f"CPU-BENCH-{arch.upper()}-MEMORY-DONE",
        "pointer": f"CPU-BENCH-{arch.upper()}-POINTER-DONE",
    }
    times = {}
    launched_ns = time.perf_counter_ns()
    with stderr_path.open("wb") as stderr:
        process = subprocess.Popen(command_for(arch, vars_path, log_path),
                                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                   stderr=stderr)
        deadline = time.monotonic() + 120
        try:
            while process.poll() is None and len(times) < len(markers):
                data = log_path.read_text(errors="replace") if log_path.exists() else ""
                now = time.perf_counter_ns()
                for phase, marker in markers.items():
                    if phase not in times and marker in data:
                        times[phase] = now
                if time.monotonic() >= deadline:
                    raise TimeoutError(f"{arch} benchmark timed out; see {log_path}")
                time.sleep(poll_ms / 1000)
            if len(times) != len(markers):
                error = stderr_path.read_text(errors="replace")[-4000:]
                serial = log_path.read_text(errors="replace")[-4000:] if log_path.exists() else ""
                raise RuntimeError(f"{arch} EFI benchmark did not complete.\n{serial}\n{error}")
        finally:
            if process.poll() is None:
                process.terminate()
            try:
                process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()

    arithmetic_ms = (times["arithmetic"] - times["start"]) / 1e6
    branch_ms = (times["branch"] - times["arithmetic"]) / 1e6
    float_ms = (times["float"] - times["branch"]) / 1e6
    memory_ms = (times["memory"] - times["float"]) / 1e6
    pointer_ms = (times["pointer"] - times["memory"]) / 1e6
    workload_ms = (times["pointer"] - times["start"]) / 1e6
    return {
        "arch": arch,
        "run": iteration,
        "qemu_start_to_guest_start_ms": (times["start"] - launched_ns) / 1e6,
        "arithmetic_30m_ms": arithmetic_ms,
        "branch_12m_ms": branch_ms,
        "float_20m_ms": float_ms,
        "memory_96mib_ms": memory_ms,
        "pointer_chase_8m_ms": pointer_ms,
        "workload_total_ms": workload_ms,
        "arithmetic_iterations_per_sec": arith_count / (arithmetic_ms / 1000),
        "branch_iterations_per_sec": branch_count / (branch_ms / 1000),
        "float_iterations_per_sec": float_count / (float_ms / 1000),
        "memory_mib_per_sec": (memory_bytes / (1024 * 1024)) / (memory_ms / 1000),
        "pointer_loads_per_sec": pointer_count / (pointer_ms / 1000),
        "host_poll_interval_ms": poll_ms,
    }


with tempfile.TemporaryDirectory(prefix="oc-arm64-cpu-bench-") as temporary:
    temporary = Path(temporary)
    for iteration in range(args.warmups + args.runs):
        order = ("x64", "arm64") if iteration % 2 == 0 else ("arm64", "x64")
        for arch in order:
            result = run_case(arch, iteration + 1, temporary)
            if iteration >= args.warmups:
                result["run"] = iteration - args.warmups + 1
                records.append(result)
            print(f"{arch}: {'warmup' if iteration < args.warmups else f'run {iteration - args.warmups + 1}'} "
                  f"workload {result['workload_total_ms']:.1f} ms", flush=True)

timestamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
args.output_dir.mkdir(parents=True, exist_ok=True)
json_path = args.output_dir / f"cpu-isa-smoke-{timestamp}.json"
csv_path = args.output_dir / f"cpu-isa-smoke-{timestamp}.csv"
summary = {}
for arch in cases:
    rows = [row for row in records if row["arch"] == arch]
    summary[arch] = {}
    fields = [key for key, value in rows[0].items()
              if key.endswith(("_ms", "_per_sec")) or key.endswith("mib_per_sec")]
    for field in fields:
        values = sorted(row[field] for row in rows)
        summary[arch][field] = {
            "n": len(values),
            "min": min(values),
            "median": statistics.median(values),
            "p95_nearest_rank": values[max(0, math.ceil(0.95 * len(values)) - 1)],
            "max": max(values),
            "stdev_sample": statistics.stdev(values) if len(values) > 1 else 0.0,
        }

metadata = {
    "created_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
    "runs_per_arch": args.runs,
    "warmups_per_arch": args.warmups,
    "host": {
        "platform": platform.platform(),
        "machine": platform.machine(),
        "processor": platform.processor(),
        "logical_cpu_count": os.cpu_count(),
    },
    "qemu_version": subprocess.run(
        [str(qemu_root / "qemu-system-aarch64"), "--version"],
        capture_output=True, text=True, check=True,
    ).stdout.splitlines()[0],
    "workload": {
        "arithmetic_iterations": arith_count,
        "branch_iterations": branch_count,
        "floating_point_iterations": float_count,
        "memory_bytes_read_and_written": memory_bytes,
        "dependent_pointer_loads": pointer_count,
        "pointer_working_set_bytes": 1_048_576 * 4,
        "guest_ram_mib": 256,
        "build_optimization": "clang -O2",
    },
    "measurement": "Host monotonic time between EFI serial markers; QEMU/UEFI startup excluded from workload phase values.",
    "limits": [
        "Both guests run in QEMU TCG; x64 is a same-ISA guest, not bare-metal execution.",
        "This is a stand-alone UEFI microbenchmark, not execution through OpenCore's current runtime provider.",
        "The workload does not model macOS, graphics, storage, HackintARM devices, or system-call behavior.",
        "Per-phase values shorter than 2 ms are below useful timing resolution.",
    ],
    "records": records,
    "summary": summary,
}
json_path.write_text(json.dumps(metadata, indent=2) + "\n")
with csv_path.open("w", newline="") as output:
    writer = csv.DictWriter(output, fieldnames=list(records[0]))
    writer.writeheader()
    writer.writerows(records)

print(f"Wrote {json_path}")
print(f"Wrote {csv_path}")
for arch, stats in summary.items():
    print(arch)
    for field, values in stats.items():
        print(f"  {field}: median={values['median']:.3f}, p95={values['p95_nearest_rank']:.3f}")
