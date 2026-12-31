#!/usr/bin/env python3
"""Build both OpenCore variants in an initialized EDK II workspace.

SPDX-License-Identifier: GPL-2.0-or-later
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", default="CLANGPDB")
    parser.add_argument("--target", default="DEBUG", choices=("DEBUG", "RELEASE", "NOOPT"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    workspace = os.environ.get("WORKSPACE")
    if not workspace:
        parser.error("initialize the EDK II workspace with edksetup first")
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    args.output.mkdir(parents=True, exist_ok=True)
    artifact = (Path(workspace) / "Build/OpenCorePkg" /
                f"{args.target}_{args.toolchain}/X64/OpenCore.efi")
    results = []
    for enabled in (False, True):
        name = "tcg" if enabled else "standard"
        command = ["build", "-a", "X64", "-b", args.target, "-t", args.toolchain,
                   "-n", str(args.jobs), "-p", "OpenCorePkg/OpenCorePkg.dsc",
                   "-m", "OpenCorePkg/Application/OpenCore/OpenCore.inf",
                   "-D", f"ARM64_QEMU_TCG_ENABLE={'TRUE' if enabled else 'FALSE'}"]
        start = time.monotonic()
        with (args.output / f"{name}.log").open("w") as log:
            subprocess.run(command, cwd=workspace, stdout=log,
                           stderr=subprocess.STDOUT, check=True)
        elapsed = time.monotonic() - start
        destination = args.output / f"OpenCore-{name}.efi"
        shutil.copyfile(artifact, destination)
        data = destination.read_bytes()
        results.append({"variant": name, "build_seconds": elapsed,
                        "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
                        "command": command})
    (args.output / "build-results.json").write_text(json.dumps(results, indent=2) + "\n")
    print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
