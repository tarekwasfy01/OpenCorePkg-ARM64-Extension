#!/usr/bin/env python3
"""Relink the local QEMU ARM system objects with a probe entry point."""
# SPDX-License-Identifier: GPL-2.0-or-later

import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def commands(ninja, build, target):
    output = subprocess.check_output(
        [ninja, "-t", "commands", target], cwd=build, text=True
    )
    return shlex.split(output.splitlines()[-1])


def compile_object(ninja, build, target, output, *flags):
    args = commands(ninja, build, target)
    output_index = args.index("-o") + 1
    if args[output_index] != target:
        raise RuntimeError(f"Unexpected object output for {target}")
    args[output_index] = output
    if "-MF" in args:
        args[args.index("-MF") + 1] = output + ".d"
    args[1:1] = flags
    subprocess.run(args, cwd=build, check=True)


def main():
    directory = Path(__file__).resolve().parent
    workspace = directory.parents[3]
    fixture = workspace / "arm64-extension"
    build = Path(os.environ.get("QEMU_BUILD", workspace / "qemu-build")).resolve()
    ninja = os.environ.get("NINJA", str(fixture / "tools/ninja"))
    target = "qemu-system-aarch64-unsigned"
    entry_object = f"{target}.p/system_main.c.o"

    with tempfile.TemporaryDirectory(prefix="opencore-tcg-") as temp:
        temp = Path(temp)
        renamed = str(temp / "QemuMain.o")
        entry = str(temp / "Entry.o")
        binary = str(temp / "qemu-system-aarch64")

        compile_object(
            ninja, build, entry_object, renamed,
            "-Dmain=OcProbeQemuMain", "-Wno-missing-prototypes",
        )
        subprocess.run(
            ["clang", "-c", str(directory / "Main.c"), "-o", entry], check=True
        )

        link_args = commands(ninja, build, target)
        output_index = link_args.index("-o") + 1
        if link_args[output_index] != target:
            raise RuntimeError("Unexpected QEMU executable output")
        link_args[output_index] = binary
        index = link_args.index(entry_object)
        link_args[index:index + 1] = [renamed, entry]
        # Keep both conditional D-Bus callers in sync with config-host.h.
        for object_path in (
            "libsystem.a.p/ui_ui-qmp-cmds.c.o",
            "libsystem.a.p/monitor_qmp-cmds.c.o",
        ):
            if object_path in link_args:
                refreshed = str(temp / Path(object_path).name)
                compile_object(ninja, build, object_path, refreshed)
                link_args[link_args.index(object_path)] = refreshed
        subprocess.run(link_args, cwd=build, check=True)

        env = dict(os.environ, QEMU_AARCH64=binary)
        result = subprocess.run(
            ["sh", str(fixture / "tests/test-tcg.sh")],
            env=env, capture_output=True, text=True, timeout=30, check=False,
        )
        print(result.stdout, end="")
        print(result.stderr, end="")
        if (
            result.returncode
            or "OPENCORE HOST PROBE ENTERED" not in result.stderr
            or "ARM64 CPU PROBE PASS" not in result.stdout
        ):
            raise SystemExit(1)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        raise SystemExit(f"Build command failed with exit status {error.returncode}") from None
