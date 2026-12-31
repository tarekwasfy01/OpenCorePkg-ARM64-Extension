#!/usr/bin/env python3
"""Build and run the QEMU TCG EFI probe in OVMF, with a bounded timeout."""
import argparse
import datetime
import json
import platform
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

port = Path(__file__).resolve().parent
workspace = port.parents[4]
parser = argparse.ArgumentParser()
parser.add_argument("--edk2", type=Path, default=workspace / "edk2-headers/MdePkg/Include")
parser.add_argument("--zig", type=Path, default=workspace / "arm64-extension/tools/zig-x86_64-macos-0.15.2/zig")
parser.add_argument("--qemu", type=Path, default=workspace / "qemu-build/qemu-system-x86_64")
parser.add_argument("--firmware", type=Path, default=workspace / "arm64-extension/build/qemu-edk2")
parser.add_argument("--tcg-library", type=Path)
parser.add_argument("--report", type=Path)
parser.add_argument("--metrics", type=Path)
args = parser.parse_args()
with tempfile.TemporaryDirectory(prefix="oc-tcg-probe-") as tmp:
    root = Path(tmp)
    build = root / "build"
    build_start = time.monotonic()
    build_command = [sys.executable, str(port / "BuildProbe.py"), "--output", str(build),
                     "--efi", "--edk2", str(args.edk2), "--zig", str(args.zig)]
    if args.tcg_library:
        build_command += ["--tcg-library", str(args.tcg_library)]
    subprocess.run(build_command, check=True)
    build_seconds = time.monotonic() - build_start
    esp = root / "esp/EFI/BOOT"
    esp.mkdir(parents=True)
    shutil.copyfile(build / "BOOTX64.EFI", esp / "BOOTX64.EFI")
    data = (args.firmware / "edk2-i386-vars.fd").read_bytes()
    (root / "vars.fd").write_bytes(data.ljust(512 * 1024, b"\xff"))
    serial = root / "serial.log"
    command = [str(args.qemu), "-L", str(args.firmware), "-M", "q35", "-accel", "tcg",
               "-m", "256", "-display", "none", "-monitor", "none",
               "-serial", f"file:{serial}",
               "-drive", f"if=pflash,format=raw,readonly=on,file={args.firmware / 'edk2-x86_64-code.fd'}",
               "-drive", f"if=pflash,format=raw,file={root / 'vars.fd'}",
               "-drive", f"format=raw,file=fat:rw:{root / 'esp'}"]
    with (root / "qemu.log").open("w") as log:
        boot_start = time.monotonic()
        proc = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT)
        output = ""
        try:
            deadline = time.monotonic() + 60
            while time.monotonic() < deadline and proc.poll() is None:
                if serial.exists():
                    output = serial.read_text(errors="replace")
                    if any(s in output for s in ("PASS QEMU A64", "FAIL QEMU", "Exception Type")):
                        break
                time.sleep(0.1)
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    boot_seconds = time.monotonic() - boot_start
    report = output + "\n" + (root / "qemu.log").read_text(errors="replace")
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(report)
    if args.metrics:
        ticks = {}
        for backend, statistic, value in re.findall(
            r"BENCH 10000 blocks (TCG|x64 C) TSC ticks (min|median|max) (\d+)", output
        ):
            ticks.setdefault(backend, {})[statistic] = int(value)
        metrics = {
            "utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
            "host": platform.platform(),
            "machine": platform.machine(),
            "qemu": subprocess.check_output([str(args.qemu), "--version"], text=True).splitlines()[0],
            "clang": subprocess.check_output(["clang", "--version"], text=True).splitlines()[0],
            "build_seconds": round(build_seconds, 3),
            "efi_test_seconds": round(boot_seconds, 3),
            "passed": "PASS QEMU A64 TCG IR x64 EFI execution" in output,
            "tcg_build": "EDK II library" if args.tcg_library else "standalone COFF objects",
            "blocks_per_trial": 10000,
            "trials": 5,
            "tsc_ticks": ticks,
            "scope": "Synthetic six-instruction fixture under OVMF/QEMU TCG; not macOS",
        }
        if ticks.get("x64 C", {}).get("median"):
            metrics["median_tcg_to_x64_c_ratio"] = round(
                ticks["TCG"]["median"] / ticks["x64 C"]["median"], 3
            )
        args.metrics.parent.mkdir(parents=True, exist_ok=True)
        args.metrics.write_text(json.dumps(metrics, indent=2) + "\n")
    print(report)
    if "PASS QEMU A64 TCG IR x64 EFI execution" not in output:
        raise SystemExit("EFI probe failed or timed out")
